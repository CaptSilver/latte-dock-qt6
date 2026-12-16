#!/usr/bin/env bash
# Starts the INSTALLED latte-dock (first on PATH) in a throwaway nested compositor with a
# scratch HOME and a seeded Default layout, lets it run LATTE_GATE_SECONDS (default 15), and
# fails on a QML load-error signature in its debug log, on the dock ending before the run is
# over for any reason (crash, missing binary, a clean early exit), or on a missing or empty log.
# Latte silences logging unless --debug is passed, so the log is what carries the errors.
# `timeout` ending the run (status 124) is the "survived" case and the only one that can pass.
#
# Run by hand after installing the package (cmake --install .); it is not a ctest entry:
#   tests/manual/qml_load_gate.sh [LOG]
#
# The dock is only ever started by the --in-session half, which refuses to run outside the
# nested session the launcher makes. main.cpp keys its lock file on $USER under the temp dir,
# which a nested session shares with the real desktop, so that half runs as its own user and
# never passes --replace (which SIGINTs whoever holds the lock).
set -u
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
SELF="$REPO/tests/manual/qml_load_gate.sh"
SIGNATURES='is not a type|Cannot call method|Cannot assign|is not installed|Unable to assign|is not a member|non-existent property|Component is not ready|error when loading applet'

run_in_session() {
    local log="$1" secs="${LATTE_GATE_SECONDS:-15}" rc grc
    if [ -z "${LATTE_NESTED_SESSION:-}" ]; then
        echo "qml_load_gate: refusing to start latte-dock without LATTE_NESTED_SESSION -- outside the nested compositor this is the real desktop and the real dock" >&2
        return 2
    fi
    [ -n "$log" ] || { echo "usage: qml_load_gate.sh --in-session LOG" >&2; return 2; }

    export USER=lattegate USERNAME=lattegate
    rm -f "${TMPDIR:-/tmp}/latte-dock.lattegate.lock"
    export QT_QPA_PLATFORM=wayland

    rm -f "$log"
    QT_FORCE_STDERR_LOGGING=1 timeout "$secs" latte-dock --debug --layout Default --log-file "$log"
    rc=$?

    echo "---- log ($log) ----"
    [ -f "$log" ] && cat -n "$log"
    echo "---- gate ----"
    if [ "$rc" -ne 124 ]; then
        echo "QML LOAD GATE: FAIL (latte-dock ended with status $rc instead of running for ${secs}s)"
        return 1
    fi
    if [ ! -s "$log" ]; then
        echo "QML LOAD GATE: FAIL (latte-dock wrote no log to $log)"
        return 1
    fi
    grep -nE "$SIGNATURES" "$log"; grc=$?
    case "$grc" in
        0) echo "QML LOAD GATE: FAIL"; return 1;;
        1) echo "QML LOAD GATE: PASS"; return 0;;
        *) echo "QML LOAD GATE: FAIL (could not read $log)"; return 1;;
    esac
}

if [ "${1:-}" = "--in-session" ]; then
    run_in_session "${2:-}"
    exit $?
fi

. "$REPO/tests/lib/nested_kwin.sh"

secs="${LATTE_GATE_SECONDS:-15}"
case "$secs" in
    ''|*[!0-9]*) echo "qml_load_gate: LATTE_GATE_SECONDS must be a whole number of seconds, got '$secs'" >&2; exit 2;;
esac

WORK="$(mktemp -d /tmp/latte-gate.XXXXXX)" || exit 2
trap 'rm -rf "$WORK"' EXIT
HOMEDIR="$WORK/home"
if [ -n "${1:-}" ]; then LOG="$(realpath -m -- "$1")"; else LOG="$WORK/gate.log"; fi

# --layout Default exits 0 at once when the layout file is missing, so seed it the way e2e does.
TEMPLATE="$REPO/shell/package/contents/templates/Default.layout.latte"
[ -r "$TEMPLATE" ] || { echo "qml_load_gate: cannot read $TEMPLATE" >&2; exit 2; }
mkdir -p "$HOMEDIR/.config/latte" || exit 2
cp "$TEMPLATE" "$HOMEDIR/.config/latte/Default.layout.latte" || exit 2
printf '[UniversalSettings]\ncurrentLayout=Default\n' > "$HOMEDIR/.config/lattedockrc" || exit 2

# launch_nested_kwin takes a script path and no arguments.
SESS="$WORK/session.sh"
printf '#!/bin/bash\nexec bash %q --in-session %q\n' "$SELF" "$LOG" > "$SESS" || exit 2
chmod +x "$SESS"

ICD="$(vulkan_icd lvp)" || exit 2
# The launcher's own timeout has to outlast the dock's run, or it would report 124 as a verdict.
launch_nested_kwin --home "$HOMEDIR" --timeout "$((secs + 75))" --env "VK_ICD_FILENAMES=$ICD" --env LP_NUM_THREADS=0 -- "$SESS"
rc=$?

if [ "$rc" -ne 0 ] && [ "$rc" -ne 1 ]; then
    echo "QML LOAD GATE: FAIL (the nested session ended with status $rc before a verdict)"
fi
exit "$rc"
