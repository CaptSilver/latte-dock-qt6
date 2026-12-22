import json
import subprocess
import sys
from pathlib import Path

TOOL = Path(__file__).resolve().parents[3] / "tools" / "qmlcov" / "report.py"


def test_loc_weighted_overall_and_by_file(tmp_path):
    catalog = {
        "units": [
            {"file": "a/Foo.qml", "name": "go", "start_line": 1, "end_line": 4,
             "loc": 4, "key": "a/Foo.qml::go@1"},
            {"file": "a/Foo.qml", "name": "stop", "start_line": 6, "end_line": 6,
             "loc": 1, "key": "a/Foo.qml::stop@6"},
        ]
    }
    cat = tmp_path / "catalog.json"
    cat.write_text(json.dumps(catalog), encoding="utf-8")
    # Only the 4-LOC unit was hit -> 4/5 = 0.8 overall.
    runlog = tmp_path / "run.txt"
    runlog.write_text('warn: __COV_TICK__:a/Foo.qml::go@1\n', encoding="utf-8")
    out = tmp_path / "cov.json"

    r = subprocess.run(
        [sys.executable, str(TOOL), "--catalog", str(cat), "--runlog", str(runlog),
         "--threshold", "0", "--json-out", str(out)],
        capture_output=True, text=True,
    )
    assert r.returncode == 0, r.stderr
    data = json.loads(out.read_text())
    assert abs(data["overall_coverage"] - 0.8) < 1e-9
    assert abs(data["by_file"]["a/Foo.qml"]["coverage"] - 0.8) < 1e-9


def _unit(file, name, line, loc=2):
    return {"file": file, "name": name, "start_line": line, "end_line": line + loc - 1,
            "loc": loc, "key": f"{file}::{name}@{line}"}


def _run_report(tmp_path, units, hit_keys, live_only_text=None, live_only_path=None):
    cat = tmp_path / "catalog.json"
    cat.write_text(json.dumps({"units": units}), encoding="utf-8")
    runlog = tmp_path / "run.txt"
    runlog.write_text("".join(f"__COV_TICK__:{k}\n" for k in hit_keys), encoding="utf-8")
    out = tmp_path / "cov.json"
    cmd = [sys.executable, str(TOOL), "--catalog", str(cat), "--runlog", str(runlog),
           "--threshold", "0", "--json-out", str(out)]
    if live_only_text is not None:
        live = tmp_path / "live-only.md"
        live.write_text(live_only_text, encoding="utf-8")
        cmd += ["--live-only", str(live)]
    if live_only_path is not None:
        cmd += ["--live-only", str(live_only_path)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    data = json.loads(out.read_text()) if out.exists() else None
    return r, data


def _section(stdout):
    head = "Zero-hit files not recorded in"
    assert head in stdout, stdout
    return stdout.split(head, 1)[1]


def test_zero_hit_files_missing_from_the_live_only_list_are_reported(tmp_path):
    units = [
        _unit("a/Listed.qml", "go", 1),
        _unit("a/Untriaged.qml", "go", 1),
        _unit("a/Partial.qml", "go", 1),
        _unit("a/Partial.qml", "stop", 5),
        _unit("a/Covered.qml", "go", 1),
    ]
    live = "- `a/Listed.qml` — needs a live dock.\n\nunrelated line\n"
    r, data = _run_report(
        tmp_path, units, ["a/Partial.qml::go@1", "a/Covered.qml::go@1"], live_only_text=live)
    assert r.returncode == 0, r.stderr
    assert data["untriaged_files"] == ["a/Untriaged.qml"]
    section = _section(r.stdout)
    assert "a/Untriaged.qml" in section
    for other in ("a/Listed.qml", "a/Partial.qml", "a/Covered.qml"):
        assert other not in section


def test_live_only_entry_for_one_unit_counts_for_the_file(tmp_path):
    units = [_unit("a/Foo.qml", "onThing", 12)]
    live = "- a/Foo.qml::onThing@12 — reason\n"
    r, data = _run_report(tmp_path, units, [], live_only_text=live)
    assert r.returncode == 0, r.stderr
    assert data["untriaged_files"] == []


def test_a_path_that_is_only_a_suffix_of_a_listed_path_is_still_reported(tmp_path):
    units = [_unit("a/Listed.qml", "go", 1)]
    live = "- `b/a/Listed.qml` — a different file.\n"
    r, data = _run_report(tmp_path, units, [], live_only_text=live)
    assert r.returncode == 0, r.stderr
    assert data["untriaged_files"] == ["a/Listed.qml"]


def test_without_a_live_only_list_nothing_is_cross_checked(tmp_path):
    units = [_unit("a/Untriaged.qml", "go", 1)]
    r, data = _run_report(tmp_path, units, [])
    assert r.returncode == 0, r.stderr
    assert "untriaged_files" not in data
    assert "Zero-hit files not recorded in" not in r.stdout


def test_a_missing_live_only_list_is_an_error(tmp_path):
    units = [_unit("a/Untriaged.qml", "go", 1)]
    missing = tmp_path / "nope.md"
    r, _ = _run_report(tmp_path, units, [], live_only_path=missing)
    assert r.returncode != 0
    assert "unrecognized arguments" not in r.stderr
    assert "nope.md" in r.stderr or "FileNotFoundError" in r.stderr
