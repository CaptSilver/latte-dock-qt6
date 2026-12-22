#!/usr/bin/env bash
# Headless interaction tests for self-contained Latte QML controls. Uses Qt Quick
# Test (qmltestrunner) to instantiate a control offscreen and synthesize real
# mouse/key events, then assert behavior — the "simulate clicking without a live
# session" layer. Pairs with qml_load_compile.sh, which only compiles.
#
# Drop new tst_*.qml cases at the top of tests/qml/ and they run automatically.
# The pkg/ subdir is excluded because those resolve their targets out of a staged
# install tree rather than the source tree; qml_pkg_test.sh runs them, and the
# coverage harness runs them again against an instrumented copy of that stage.
#
# Usage:
#   ctest -R qmlinteraction
# or by hand, against an existing staged install:
#   STAGE=<staged install> tests/manual/qml_interaction_test.sh
set -u

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
. "$REPO/tests/lib/stage_qml.sh"
# Cases that instantiate real indicator QML pull in org.kde.latte.core and
# org.kde.latte.components, and those resolve only from an installed module tree -- without
# one the tests fail on "module is not installed" anywhere the dock is not already installed
# system wide, which is every clean checkout and every CI runner. The shellpackage ctest
# fixture stages that tree once for every gate that needs it.
STAGE="${STAGE:?set STAGE to a staged install; ctest passes it from the shellpackage fixture}"
QMLTESTRUNNER="${QMLTESTRUNNER:-/usr/lib64/qt6/bin/qmltestrunner}"
# Where Qt's own QML modules live. ctest passes the QT_INSTALL_QML it probed for the plasmoid
# modules, so this script and that probe look in the same place.
LATTE_QT_QML_DIR="${LATTE_QT_QML_DIR:-/usr/lib64/qt6/qml}"

export QT_QPA_PLATFORM=offscreen

if [ ! -d "$STAGE/usr/share/plasma" ]; then
    echo "no staged install at $STAGE (expected the shellpackage fixture to provide it)"; exit 2
fi
QMLREL="$(stage_qml_rel "$STAGE")" || exit 2

# Run each top-level leaf/interaction test as its own qmltestrunner process.
# A single -input on the tests/qml directory would recurse into pkg/ (coverage)
# and _covself/ (fixture); multiple -input flags only honor the last file. A
# per-file loop sidesteps both while keeping each test running from its real
# repo location so its relative resource URLs still resolve.
#
# Import order matters: qmltestrunner gives the LAST -import the highest
# priority, so the staged tree has to come after the system one or a stale
# installed copy of org.kde.latte.* wins over what was just built.
status=0
for t in "$REPO"/tests/qml/tst_*.qml; do
    echo "== ${t##*/} =="
    "$QMLTESTRUNNER" -input "$t" \
        -import "$LATTE_QT_QML_DIR" \
        -import "$STAGE/$QMLREL" \
        -import "$REPO/tests/qml" || status=1
done
exit "$status"
