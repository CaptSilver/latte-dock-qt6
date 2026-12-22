from __future__ import annotations

"""Rewrite staged install paths in a coverage catalog to repo-relative paths.

The QML coverage harness instruments the staged install tree so that
org.kde.latte.* module imports resolve at test time. The resulting catalog
keys carry staged paths like:

    usr/share/plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/Foo.qml

This tool rewrites those to the stable, readable repo-relative form:

    plasmoid/package/contents/ui/Foo.qml

Entries that don't match any staged prefix pass through unchanged.
"""

import argparse
import json
import re
import sys
from pathlib import Path

# Staged prefix -> repo-relative prefix for the package trees, whose install location does not
# depend on the platform. The org.kde.latte QML modules install under ECM's QML dir, which
# differs between distros, so their prefixes are built from the caller's --qml-rel.
PACKAGE_PREFIXES: list[tuple[str, str]] = [
    (
        "usr/share/plasma/plasmoids/org.kde.latte.plasmoid/contents",
        "plasmoid/package/contents",
    ),
    (
        "usr/share/plasma/plasmoids/org.kde.latte.containment/contents",
        "containment/package/contents",
    ),
    (
        "usr/share/plasma/shells/org.kde.latte.shell/contents",
        "shell/package/contents",
    ),
]

MODULES = ("components", "core", "abilities")


def prefix_map(qml_rel: str) -> list[tuple[str, str]]:
    """The staged -> repo-relative prefixes for a stage whose QML modules live in qml_rel."""
    qml_rel = qml_rel.rstrip("/")
    modules = [
        (f"{qml_rel}/org/kde/latte/{name}", f"declarativeimports/{name}") for name in MODULES
    ]
    # Sort by descending length so the longest match wins if prefixes ever overlap.
    return sorted(PACKAGE_PREFIXES + modules, key=lambda pair: len(pair[0]), reverse=True)


def remap(s: str, prefixes: list[tuple[str, str]]) -> str:
    for staged, repo in prefixes:
        if s.startswith(staged):
            return repo + s[len(staged):]
    return s


# The staged run's __COV_TICK__ keys carry staged install prefixes too, so the
# runlog needs the same remap as the catalog or report.py can't match a staged
# tick to its (already repo-relative) catalog unit.
_TICK = re.compile(r"(__COV_TICK__:)([^\s\"]+)")


def remap_runlog(text: str, prefixes: list[tuple[str, str]]) -> str:
    return _TICK.sub(lambda m: m.group(1) + remap(m.group(2), prefixes), text)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Rewrite staged install paths in a QML coverage catalog (or runlog) to repo-relative paths."
    )
    parser.add_argument(
        "--qml-rel", required=True,
        help="Stage-relative directory holding the org.kde.latte QML modules (for example usr/lib/x86_64-linux-gnu/qt6/qml).",
    )
    parser.add_argument(
        "--catalog", action="append", default=[],
        help="Input catalog JSON file. May be repeated to merge multiple catalogs.",
    )
    parser.add_argument("--out", help="Output path for the merged, remapped catalog.")
    parser.add_argument(
        "--runlog",
        help="Input runlog whose __COV_TICK__ keys should be remapped to repo-relative.",
    )
    parser.add_argument("--runlog-out", help="Output path for the remapped runlog.")
    args = parser.parse_args(argv)
    prefixes = prefix_map(args.qml_rel)

    if args.runlog:
        if not args.runlog_out:
            parser.error("--runlog requires --runlog-out")
        text = Path(args.runlog).read_text(encoding="utf-8", errors="replace")
        Path(args.runlog_out).write_text(remap_runlog(text, prefixes), encoding="utf-8")
        return 0

    if not args.catalog or not args.out:
        parser.error("catalog mode requires --catalog and --out")

    seen: dict[str, bool] = {}
    merged_units: list[dict] = []
    for path in args.catalog:
        catalog = json.loads(Path(path).read_text(encoding="utf-8"))
        for unit in catalog.get("units", []):
            unit["file"] = remap(unit["file"], prefixes)
            unit["key"] = remap(unit["key"], prefixes)
            if unit["key"] not in seen:
                seen[unit["key"]] = True
                merged_units.append(unit)

    Path(args.out).write_text(json.dumps({"units": merged_units}, indent=2), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
