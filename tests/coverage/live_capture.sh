#!/usr/bin/env bash
# Live-dock C++ coverage capture. Runs the INSTRUMENTED latte-dock under a nested
# kwin_wayland, drives it over DBus (add/query/remove a widget), then exits it
# cleanly with SIGINT so LLVM flushes profraw. Merges that with the headless test
# profraw and reports combined whole-app coverage — the only thing that exercises
# the live runtime core (view/positioner/lattecorona/visibilitymanager).
#
# Run AFTER cxx_coverage.sh has built build-coverage and produced the headless profraw:
#   tests/coverage/cxx_coverage.sh && tests/coverage/live_capture.sh
#
# This is NOT part of the ratcheted gate (run.sh) — the nested compositor is too
# flaky to gate on. It is an on-demand measurement of how far the live run climbs
# the whole-app number. WIDGET= overrides the widget added.
set -u
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
. "$REPO/tests/lib/nested_kwin.sh"
. "$REPO/tests/lib/cxx_cov.sh"
. "$REPO/tests/lib/stage_qml.sh"
COV="${COV_DIR:-$REPO/build-coverage}"
OUT="${OUT:-$REPO/build/_coverage}"
DOCK="$COV/bin/latte-dock"
WIDGET="${WIDGET:-org.kde.plasma.systemmonitor}"
mkdir -p "$OUT"

[ -x "$DOCK" ] || { echo "no instrumented dock at $DOCK — run cxx_coverage.sh first"; exit 2; }
# Checked before the nested run, not after it: a missing headless profile would otherwise only
# show once the install stage and up to three minutes under kwin were spent.
compgen -G "$COV/coverage/*.profraw" >/dev/null \
    || { echo "FAIL: no headless profraw in $COV/coverage -- run cxx_coverage.sh first"; exit 2; }

WORK="$(mktemp -d /tmp/latte-live.XXXXXX)"
STAGE="$WORK/stage"; HOMEDIR="$WORK/home"; LIVEDIR="$WORK/profraw"
mkdir -p "$HOMEDIR/.config/latte" "$LIVEDIR"
trap 'rm -rf "$WORK"' EXIT

echo "== stage the instrumented install tree =="
DESTDIR="$STAGE" cmake --install "$COV" >"$WORK/install.log" 2>&1 \
    || { echo "stage install failed"; tail -10 "$WORK/install.log"; exit 2; }
# Derived before the heredoc below: the session script is written with this expanded.
QMLREL="$(stage_qml_rel "$STAGE")" || exit 2

SESS="$WORK/session.sh"
cat > "$SESS" <<EOF
#!/bin/bash
set -u
export USER=lattelive USERNAME=lattelive
export QT_QPA_PLATFORM=wayland
export XDG_DATA_DIRS="$STAGE/usr/share:\${XDG_DATA_DIRS:-/usr/share}"
export QML_IMPORT_PATH="$STAGE/$QMLREL" QML2_IMPORT_PATH="$STAGE/$QMLREL"
# one profraw per process; %p keeps forks distinct.
export LLVM_PROFILE_FILE="$LIVEDIR/dock-%p.profraw"
"$DOCK" --debug --layout Default --log-file "$WORK/dock.log" >"$WORK/dock.out" 2>&1 &
DOCKPID=\$!
. "$REPO/tests/lib/dockctl.sh"

wait_for_dock \$DOCKPID 30 5 || { echo "RESULT: dock-never-came-up"; tail -20 "$WORK/dock.log"; exit 1; }

# Drive a spread of runtime paths: enumerate, add a widget, re-enumerate, remove it.
dctl layouts >/dev/null 2>&1
if dock_add_remove_applet "$WIDGET"; then : > "$WORK/drive.ok"; fi

# Clean exit so LLVM's atexit writes profraw (SIGTERM/kill would skip it). main.cpp's
# SIGINT handler calls qGuiApp->exit() -> app.exec() returns -> normal shutdown.
kill -INT \$DOCKPID
for i in \$(seq 1 20); do kill -0 \$DOCKPID 2>/dev/null || break; sleep 1; done
kill -0 \$DOCKPID 2>/dev/null && kill -INT \$DOCKPID && sleep 3
echo "RESULT: dock exited"
EOF
chmod +x "$SESS"

echo "== run the instrumented dock under nested kwin =="
ICD="$(vulkan_icd lvp)" || exit 2
# The exit code is ignored on purpose: this run is judged on whether the dock flushed profraw,
# not on how the session ended.
launch_nested_kwin --home "$HOMEDIR" --width 1280 --height 800 --timeout 180 \
  --env "VK_ICD_FILENAMES=$ICD" --env LP_NUM_THREADS=0 \
  -- "$SESS"

shopt -s nullglob
live=("$LIVEDIR"/*.profraw)
[ "${#live[@]}" -gt 0 ] || { echo "FAIL: no profraw written (dock did not exit cleanly)"; exit 1; }
echo "== captured ${#live[@]} live profraw =="

# Combined number = headless test profraw + live dock profraw, exported over the
# test binaries AND the dock binary (the dock carries every app object).
echo "== merge headless + live =="
hl=("$COV"/coverage/*.profraw)
llvm-profdata merge -sparse "${hl[@]}" "${live[@]}" -o "$WORK/combined.profdata"

echo "== export combined =="
cxx_cov_export "$COV" "$WORK/combined.profdata" "$DOCK" > "$OUT/cxx-live-export.json" || exit $?
cxx_cov_report "$REPO" "$OUT/cxx-live-export.json" "$OUT/cxx-live-cov.json" || exit $?

hp=$(python3 -c "import json;print(f\"{json.load(open('$OUT/cxx-cov.json'))['overall_coverage']*100:.2f}\")" 2>/dev/null || echo "n/a")
lp=$(python3 -c "import json;print(f\"{json.load(open('$OUT/cxx-live-cov.json'))['overall_coverage']*100:.2f}\")")
echo "== C++ whole-app: headless ${hp}%  ->  headless+live ${lp}% =="
if [ ! -e "$WORK/drive.ok" ]; then
    echo "FAIL: the add/remove drive did not complete (see the RESULT line above) -- the live number leaves those paths out"
    exit 1
fi
