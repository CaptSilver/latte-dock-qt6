import json
import subprocess
import sys
from pathlib import Path

TOOL = Path(__file__).resolve().parents[1] / "remap_catalog.py"
QML_REL = "usr/lib64/qt6/qml"


def test_remaps_staged_keys_to_repo_relative(tmp_path):
    cat = {
        "units": [
            {"file": "usr/share/plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/TasksExtendedManager.qml",
             "name": "addToBuffer", "start_line": 10, "end_line": 14, "loc": 5,
             "key": "usr/share/plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/TasksExtendedManager.qml::addToBuffer@10"},
            {"file": "usr/lib64/qt6/qml/org/kde/latte/components/CheckBox.qml",
             "name": "onClicked", "start_line": 3, "end_line": 5, "loc": 3,
             "key": "usr/lib64/qt6/qml/org/kde/latte/components/CheckBox.qml::onClicked@3"},
            {"file": "tests/qml/_covself/CovSelf.qml",
             "name": "covSelfCovered", "start_line": 6, "end_line": 9, "loc": 4,
             "key": "tests/qml/_covself/CovSelf.qml::covSelfCovered@6"},
        ]
    }
    src = tmp_path / "catalog.json"
    src.write_text(json.dumps(cat), encoding="utf-8")
    out = tmp_path / "remapped.json"
    r = subprocess.run([sys.executable, str(TOOL), "--qml-rel", QML_REL,
                        "--catalog", str(src), "--out", str(out)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    data = json.loads(out.read_text())
    files = {u["file"] for u in data["units"]}
    keys = {u["key"] for u in data["units"]}
    assert "plasmoid/package/contents/ui/TasksExtendedManager.qml" in files
    assert "plasmoid/package/contents/ui/TasksExtendedManager.qml::addToBuffer@10" in keys
    assert "declarativeimports/components/CheckBox.qml" in files
    # Already-repo-relative entries (e.g. the _covself fixture) pass through unchanged.
    assert "tests/qml/_covself/CovSelf.qml" in files


def test_merges_multiple_catalogs_dedup_by_key(tmp_path):
    staged = {"units": [
        # Unique to the staged catalog — only present if the first catalog is actually merged.
        {"file": "usr/share/plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/Unique.qml",
         "name": "onLoad", "start_line": 1, "end_line": 2, "loc": 2,
         "key": "usr/share/plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/Unique.qml::onLoad@1"},
        {"file": "usr/lib64/qt6/qml/org/kde/latte/components/CheckBox.qml",
         "name": "onClicked", "start_line": 3, "end_line": 5, "loc": 3,
         "key": "usr/lib64/qt6/qml/org/kde/latte/components/CheckBox.qml::onClicked@3"},
    ]}
    covself = {"units": [
        {"file": "tests/qml/_covself/CovSelf.qml", "name": "covSelfCovered",
         "start_line": 6, "end_line": 9, "loc": 4,
         "key": "tests/qml/_covself/CovSelf.qml::covSelfCovered@6"},
        # duplicate of the staged CheckBox entry but already repo-relative — must dedup to one
        {"file": "declarativeimports/components/CheckBox.qml", "name": "onClicked",
         "start_line": 3, "end_line": 5, "loc": 3,
         "key": "declarativeimports/components/CheckBox.qml::onClicked@3"},
    ]}
    c1 = tmp_path / "staged.json"; c1.write_text(json.dumps(staged), encoding="utf-8")
    c2 = tmp_path / "covself.json"; c2.write_text(json.dumps(covself), encoding="utf-8")
    out = tmp_path / "merged.json"
    r = subprocess.run([sys.executable, str(TOOL), "--qml-rel", QML_REL,
                        "--catalog", str(c1), "--catalog", str(c2), "--out", str(out)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    data = json.loads(out.read_text())
    keys = [u["key"] for u in data["units"]]
    # The staged-only entry must appear, remapped (proves first catalog was processed).
    assert "plasmoid/package/contents/ui/Unique.qml::onLoad@1" in keys
    # staged CheckBox remaps to repo-relative, which now equals the covself dup -> one entry
    assert keys.count("declarativeimports/components/CheckBox.qml::onClicked@3") == 1
    assert "tests/qml/_covself/CovSelf.qml::covSelfCovered@6" in keys
    assert len(data["units"]) == 3
    # No staged install paths survive remapping.
    assert not any("usr/" in u["file"] for u in data["units"])


def test_remaps_runlog_tick_keys_to_repo_relative(tmp_path):
    # A staged tick carries the install prefix; an already-repo-relative tick
    # (mirror run / _covself) must pass through untouched; non-tick lines stay.
    runlog = (
        "QWARN  : qml: __COV_TICK__:usr/share/plasma/plasmoids/"
        "org.kde.latte.plasmoid/contents/ui/TasksExtendedManager.qml::addToBuffer@10\n"
        "PASS   : some::test()\n"
        "QWARN  : qml: __COV_TICK__:tests/qml/_covself/CovSelf.qml::covSelfCovered@6\n"
        "QWARN  : qml: __COV_TICK__:usr/lib64/qt6/qml/org/kde/latte/components/CheckBox.qml::onClicked@3\n"
    )
    src = tmp_path / "run.txt"
    src.write_text(runlog, encoding="utf-8")
    out = tmp_path / "run-remapped.txt"
    r = subprocess.run([sys.executable, str(TOOL), "--qml-rel", QML_REL,
                        "--runlog", str(src), "--runlog-out", str(out)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    text = out.read_text()
    assert ("__COV_TICK__:plasmoid/package/contents/ui/TasksExtendedManager.qml"
            "::addToBuffer@10") in text
    assert "__COV_TICK__:declarativeimports/components/CheckBox.qml::onClicked@3" in text
    # Repo-relative ticks and plain lines survive unchanged.
    assert "__COV_TICK__:tests/qml/_covself/CovSelf.qml::covSelfCovered@6" in text
    assert "PASS   : some::test()" in text
    # No staged prefixes leak through.
    assert "usr/share/plasma" not in text
    assert "usr/lib64/qt6" not in text


def test_runlog_requires_runlog_out(tmp_path):
    src = tmp_path / "run.txt"
    src.write_text("nothing\n", encoding="utf-8")
    r = subprocess.run([sys.executable, str(TOOL), "--qml-rel", QML_REL, "--runlog", str(src)],
                       capture_output=True, text=True)
    assert r.returncode != 0
    assert "runlog-out" in r.stderr


def test_remaps_module_keys_under_the_given_qml_dir(tmp_path):
    # The module dir is whatever the stage's install put there, not always lib64.
    rel = "usr/lib/x86_64-linux-gnu/qt6/qml"
    key = rel + "/org/kde/latte/components/CheckBox.qml::onClicked@3"
    cat = {"units": [{"file": rel + "/org/kde/latte/components/CheckBox.qml",
                      "name": "onClicked", "start_line": 3, "end_line": 5, "loc": 3,
                      "key": key}]}
    src = tmp_path / "catalog.json"
    src.write_text(json.dumps(cat), encoding="utf-8")
    out = tmp_path / "remapped.json"
    # A trailing slash on the argument must not break the match.
    r = subprocess.run([sys.executable, str(TOOL), "--qml-rel", rel + "/",
                        "--catalog", str(src), "--out", str(out)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    unit = json.loads(out.read_text())["units"][0]
    assert unit["file"] == "declarativeimports/components/CheckBox.qml"
    assert unit["key"] == "declarativeimports/components/CheckBox.qml::onClicked@3"

    run = tmp_path / "run.txt"
    run.write_text("QWARN  : qml: __COV_TICK__:" + key + "\n", encoding="utf-8")
    run_out = tmp_path / "run-remapped.txt"
    r = subprocess.run([sys.executable, str(TOOL), "--qml-rel", rel,
                        "--runlog", str(run), "--runlog-out", str(run_out)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    assert ("__COV_TICK__:declarativeimports/components/CheckBox.qml::onClicked@3"
            in run_out.read_text())


def test_qml_rel_is_required(tmp_path):
    src = tmp_path / "catalog.json"
    src.write_text(json.dumps({"units": []}), encoding="utf-8")
    r = subprocess.run([sys.executable, str(TOOL), "--catalog", str(src),
                        "--out", str(tmp_path / "out.json")],
                       capture_output=True, text=True)
    assert r.returncode != 0
    assert "qml-rel" in r.stderr
