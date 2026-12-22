#!/usr/bin/env bash
# Drops the Stage singleton into a staged install so the package tests can resolve
# their targets through it. Both the coverage harness and the plain qmlpkg runner
# call this, so the two cannot drift.
#
# Usage: drop_stage_module.sh <stage-dir>
set -u

STAGE="${1:?usage: drop_stage_module.sh <stage-dir>}"
HERE="$(cd "$(dirname "$0")" && pwd)"

. "$HERE/../lib/stage_qml.sh"

QMLREL="$(stage_qml_rel "$STAGE")" || exit 2

mkdir -p "$STAGE/Stage"
cp "$HERE/stage-module/qmldir" "$STAGE/Stage/qmldir"
sed "s|@QMLREL@|$QMLREL|g" "$HERE/stage-module/Stage.qml.in" > "$STAGE/Stage/Stage.qml"
echo "$QMLREL"
