# Coverage gate

Measures line-level coverage for C++ (Clang source-based) and QML (execution
tracer), verifies the harness counts correctly, and ratchets against committed
baselines. Needs clang + llvm-tools, pytest and the Qt6/KF6 build dependencies on the path.

## Run

    tests/coverage/run.sh

- `cxx_coverage.sh` — clang coverage build → ctest with profraw → `llvm-cov export` → `cxx-cov.json`
- `qml_coverage.sh` — instrument a repo-relative mirror of the QML → run Qt Quick Test → `qml-cov.json`
  (the report also lists zero-hit files that `live-only.md` does not mention: `untriaged_files` in the JSON)
- `verify_harness.py` — fails unless the self-test fixtures (`selftest/covself.cpp`,
  `tests/qml/_covself/CovSelf.qml`) report partial coverage, proving the harness can
  tell executed from unexecuted code
- `ratchet.py` — fails if coverage drops more than 0.5pp below the committed baseline

These scripts have their own tests in `pytests/`. ctest runs them as `coveragepytests`; by hand:

    python3 -m pytest -p no:cacheprovider tests/coverage/pytests

The coverage build runs them too, but `cxx_coverage.sh` carries on after test failures, so a red
`coveragepytests` there does not stop the gate.

## Live-dock capture (on demand, not gated)

    tests/coverage/cxx_coverage.sh && tests/coverage/live_capture.sh

`live_capture.sh` runs the **instrumented** dock under a nested `kwin_wayland`, drives it over
DBus (add/query/remove a widget), and exits it with SIGINT so LLVM flushes profraw (a plain
`kill` would skip the `atexit` write). It merges that with the headless test profraw and reports
combined whole-app coverage. This is the **only** thing that exercises the live runtime core
(`view`/`positioner`/`lattecorona`/`visibilitymanager`): one add/remove session takes whole-app C++
from ~18% to ~34%. It is deliberately **not** part of `run.sh` — the nested compositor is too flaky
to ratchet on — so it's an on-demand climb measurement, not a gate. Richer scripted interactions
(edit mode, config, layout switch) cover more.

The script prints the number and then exits non-zero when the add/remove drive did not complete
(the `RESULT:` line from the session names the step that failed), because that number leaves
those paths out.

## Rebaseline (after intentionally changing coverage)

    LATTE_COVERAGE_REFRESH=1 tests/coverage/run.sh

Commit the updated `.cxx-baseline.json` / `.qml-baseline.json`.

## Scope

`LATTE_COVERAGE` instruments the **whole `latte-dock` app target**, not just the sources
compiled into a test. So the C++ number is real whole-app line coverage: every app file
counts, and the Corona-coupled core (`view.cpp`, `lattecorona.cpp`, `positioner`, the
settings dialogs, …) sits at or near 0% until the live-dock capture exercises it — that
is honest, not a gap in the harness. The behavioral tests that link the app objects
(`universalsettingstest`, `viewsmodeltest`, …) contribute their coverage because those
objects are now instrumented; they are listed in `_latte_cov_targets` so their binaries
emit profile data and join the export object set.

## Target

Both numbers climb toward 90%+, from very different starting points: QML is already in the
60s (whole production-QML coverage), C++ starts low because the live-only runtime now counts
in its denominator. The ratchet only prevents backsliding; raising C++ means more headless
tests for the decoupleable logic plus the **live-dock capture** for the runtime core (the
only thing that exercises `view`/`positioner`/`visibilitymanager`). Not measured: standalone
`.js` files (the tracer instruments `.qml` only).
